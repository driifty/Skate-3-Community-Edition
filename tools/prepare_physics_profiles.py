#!/usr/bin/env python3
"""Build the board and skater physics profiles from the user's own Skate 3 files.

Usage: python -B tools/prepare_physics_profiles.py GAME [--private DIR] [--tools DIR]
  GAME     default.xex, the extracted game folder, or its data/ folder
  --tools  folder holding skate3_board_profile.exe / skate3_skater_profile.exe
           (default: newest under build*/ or work/*/; build with
           cmake -S . -B work/physics-tools-build -DSKATE3_BUILD_PHYSICS_ATTRIB_TOOLS=ON)

Outputs (all private):
  phys_tpose.txt        the 24 PHYS_TPOSE bone records, read straight from retail
                        data/anim/OnBoard.abin (in data/big/miscload.big). Replaces the old route
                        through the Rust tooling's physics-skeletons.json.
  skater-drives.s3skel  skate3_skater_profile DB.big phys_tpose.txt (S3SKEL04)
  board-v4.s3deck       skate3_board_profile DB.big deck.s3deck (S3DECK04), only when the legacy
                        S3DECK01 seed deck.s3deck is present: its generator is not in any local
                        tree, so this one input is still a carried-over seed.
New files are written beside the old ones first and only replace them when they differ.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))
from retail_paths import big_extract, game_data_dir  # noqa: E402

# RECOVERED: retail OnBoard.abin identity and the PHYS_TPOSE skeleton record inside it
# (kind-5 record at 11296: 64-byte header, then 24 bone records of 28 big-endian words).
ONBOARD_SHA = "30aa324d6d7c51c325d53e9268c1ad91783b0154d21bbef5dc5a61eae8333bd7"
PHYS_TPOSE_OFFSET = 11296
BONE_WORDS = 28
# Bone order of the record (schema names; the bank stores name hashes, not strings).
PHYS_BONES = ("SKATEBOARD_ROOT", "NECK1", "NECK", "LEFTHAND", "LEFTFOREARM", "LEFTARM", "LEFTSHOULDER",
              "RIGHTHAND", "RIGHTFOREARM", "RIGHTARM", "RIGHTSHOULDER", "SPINE3", "SPINE2", "SPINE1", "SPINE",
              "LEFTTOEBASE", "LEFTFOOT", "LEFTLEG", "LEFTUPLEG", "RIGHTTOEBASE", "RIGHTFOOT", "RIGHTLEG",
              "RIGHTUPLEG", "HIPS")


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def find_tools(explicit: Path | None) -> Path:
    if explicit:
        return explicit
    found = [p.parent for pattern in ("build*/**/skate3_skater_profile.exe", "work/*/**/skate3_skater_profile.exe")
             for p in ROOT.glob(pattern) if p.is_file()]
    if not found:
        raise SystemExit("skate3_skater_profile not built (configure with -DSKATE3_BUILD_PHYSICS_ATTRIB_TOOLS=ON)")
    return max(found, key=lambda p: (p / "skate3_skater_profile.exe").stat().st_mtime)


def phys_tpose_text(onboard: bytes) -> str:
    if sha256(onboard) != ONBOARD_SHA:
        raise SystemExit("OnBoard.abin is not the recorded retail file; PHYS_TPOSE offsets are pinned to it")
    header = struct.unpack_from(">16I", onboard, PHYS_TPOSE_OFFSET)
    if header[1] != 5 or header[12] != len(PHYS_BONES):
        raise SystemExit(f"Unexpected PHYS_TPOSE record header at {PHYS_TPOSE_OFFSET}")
    lines = [f"S3BONES1 {ONBOARD_SHA} {PHYS_TPOSE_OFFSET}"]
    for i, name in enumerate(PHYS_BONES):
        at = PHYS_TPOSE_OFFSET + 64 + i * BONE_WORDS * 4
        words = struct.unpack_from(f">{BONE_WORDS}I", onboard, at)
        lines.append(f"BONE {name} {at} " + " ".join(f"{w:08x}" for w in words))
    return "\n".join(lines) + "\n"


def install(new: Path, target: Path, report: dict, key: str) -> None:
    data = new.read_bytes()
    same = target.is_file() and target.read_bytes() == data
    if not same:
        new.replace(target)
    else:
        new.unlink()
    report[key] = {"path": str(target), "sha256": sha256(data), "changed": not same}
    print(f"PREPARE_PHYSICS {target.name}: {'unchanged' if same else 'written'}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("game", type=Path)
    ap.add_argument("--private", type=Path, default=ROOT / "private")
    ap.add_argument("--tools", type=Path)
    args = ap.parse_args()
    data = game_data_dir(args.game)
    private = args.private.resolve()
    if "private" not in {p.lower() for p in private.parts}:
        raise SystemExit("Physics profiles must stay under a private/ folder")
    private.mkdir(parents=True, exist_ok=True)
    tools = find_tools(args.tools)
    db = data / "big" / "db.big"
    report: dict = {"game_data": str(data), "tools": str(tools)}

    with tempfile.TemporaryDirectory() as scratch:
        onboard_path = Path(scratch) / "OnBoard.abin"
        subprocess.run([str(big_extract()), str(data / "big" / "miscload.big"), "data/anim/OnBoard.abin",
                        str(onboard_path)], check=True, stdout=subprocess.DEVNULL)
        text = phys_tpose_text(onboard_path.read_bytes())
    tpose_new = private / "phys_tpose.txt.new"
    tpose_new.write_text(text, encoding="ascii", newline="\r\n")  # matches the original Windows-written file
    install(tpose_new, private / "phys_tpose.txt", report, "phys_tpose")

    skel_new = private / "skater-drives.s3skel.new"
    skel_new.unlink(missing_ok=True)
    subprocess.run([str(tools / "skate3_skater_profile.exe"), str(db), str(private / "phys_tpose.txt"), str(skel_new)],
                   check=True, stdout=subprocess.DEVNULL)
    install(skel_new, private / "skater-drives.s3skel", report, "skater_drives")

    seed = private / "deck.s3deck"
    if seed.is_file() and seed.read_bytes()[:8] == b"S3DECK01":
        deck_new = private / "board-v4.s3deck.new"
        deck_new.unlink(missing_ok=True)
        subprocess.run([str(tools / "skate3_board_profile.exe"), str(db), str(seed), str(deck_new)],
                       check=True, stdout=subprocess.DEVNULL)
        install(deck_new, private / "board-v4.s3deck", report, "board_v4")
        report["deck_seed"] = {"path": str(seed), "sha256": sha256(seed.read_bytes()), "note": "carried-over S3DECK01 seed"}
    else:
        report["board_v4"] = "skipped: no S3DECK01 seed (private/deck.s3deck); its generator is missing"
        print("PREPARE_PHYSICS board-v4.s3deck: skipped (no S3DECK01 seed)")
    (private / "prepare-physics.json").write_text(json.dumps(report, indent=1), encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
