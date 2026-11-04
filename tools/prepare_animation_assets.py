#!/usr/bin/env python3
"""Build the skater rig and ollie animation inputs from the user's own Skate 3 files.

Usage: python -B tools/prepare_animation_assets.py GAME [--private DIR] [--tools DIR]
  GAME     default.xex, the extracted game folder, or its data/ folder
  --tools  folder holding skate3_skater_rig_export / skate3_ollie_clip_export / skate3_ollie_pose_export
           (default: newest under build*/ or work/*/; build with
           cmake -S . -B work/anim-export-build -DSKATE3_BUILD_ANIMATION=ON -DSKATE3_BUILD_ASSET_EXPORTS=ON)

Needs <private>/phys_tpose.txt (tools/prepare_physics_profiles.py, installer step `physics`).
Outputs (all private), from retail data/big/miscload.big -> data/anim/{OnBoard,OffBoard}.abin:
  skater-rig.s3rig, skater-parents.s3parents   RIG_TPOSE part transforms and physical parents
  ollie.s3clips                                ollie trees/clips metadata
  ollie.s3pose                                 60 Hz COM / board / part poses of the ollie clips
These replace the Rust harnesses tools/skater_rig_export, ollie_clip_export and ollie_pose_export
(C++ ports in tools/anim_export, byte-identical output). New files only replace old ones when they differ.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))
from retail_paths import big_extract, game_data_dir  # noqa: E402

BANKS = {"OnBoard": "30aa324d6d7c51c325d53e9268c1ad91783b0154d21bbef5dc5a61eae8333bd7",
         "OffBoard": "4c7e33fd054b621f24ca9394d29b82ee40108700a7b8cc6ce1dc9aa4f5a5e00d"}
# The trees and clips the deck viewer's ollie runner and deck lab use (same lists as the existing files).
CLIP_ROOTS = ("B_OLLIE_G", "B_OLLIE_A", "R_ANTIC_OLLIE_N_0_INTO", "R_ANTIC_OLLIE_N_0_CYC")
POSE_CLIPS = ("OLLIE_LOW_G", "OLLIE_HIGH_G", "OLLIE_LOW_A", "OLLIE_HIGH_A", "R_ANTIC_OLLIE_N_0_CYC",
              "R_IDLE_RIDE_N_0_CYC", "R_ANTIC_CROUCH_HIGHOLLIE_N_0_INTO", "L_LAND_HIGH_LOOSE_1_N")


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def find_tools(explicit: Path | None) -> Path:
    if explicit:
        return explicit
    found = [p.parent for pattern in ("build*/**/skate3_ollie_pose_export.exe", "work/*/**/skate3_ollie_pose_export.exe")
             for p in ROOT.glob(pattern) if p.is_file()]
    if not found:
        raise SystemExit("Animation exporters not built (configure with -DSKATE3_BUILD_ANIMATION=ON -DSKATE3_BUILD_ASSET_EXPORTS=ON)")
    return max(found, key=lambda p: (p / "skate3_ollie_pose_export.exe").stat().st_mtime)


def install(new: Path, target: Path, report: dict) -> None:
    same = target.is_file() and target.read_bytes() == new.read_bytes()
    digest = sha256(new)
    if same:
        new.unlink()
    else:
        new.replace(target)
    report[target.name] = {"sha256": digest, "changed": not same}
    print(f"PREPARE_ANIMATION {target.name}: {'unchanged' if same else 'written'}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("game", type=Path)
    ap.add_argument("--private", type=Path, default=ROOT / "private")
    ap.add_argument("--tools", type=Path)
    args = ap.parse_args()
    data = game_data_dir(args.game)
    private = args.private.resolve()
    if "private" not in {p.lower() for p in private.parts}:
        raise SystemExit("Animation inputs must stay under a private/ folder")
    tpose = private / "phys_tpose.txt"
    if not tpose.is_file():
        raise SystemExit("Missing phys_tpose.txt; run tools/prepare_physics_profiles.py (installer step physics) first")
    tools = find_tools(args.tools)
    report: dict = {"game_data": str(data), "tools": str(tools)}

    # The C++ bank loader reads <asset root>/private/stock/data/anim/*.abin.
    asset_root = private / "anim-stage"
    anim = asset_root / "private" / "stock" / "data" / "anim"
    anim.mkdir(parents=True, exist_ok=True)
    for name, expected in BANKS.items():
        target = anim / f"{name}.abin"
        target.unlink(missing_ok=True)
        subprocess.run([str(big_extract()), str(data / "big" / "miscload.big"), f"data/anim/{name}.abin", str(target)],
                       check=True, stdout=subprocess.DEVNULL)
        if sha256(target) != expected:
            raise SystemExit(f"{name}.abin is not the recorded retail bank")

    def run(exe: str, *outputs: Path, extra: tuple = (), before: tuple = ()) -> None:
        for o in outputs:
            o.unlink(missing_ok=True)
        subprocess.run([str(tools / f"{exe}.exe"), str(asset_root), *map(str, before), *map(str, outputs), *extra],
                       check=True, stdout=subprocess.DEVNULL)

    rig, parents = private / "skater-rig.s3rig.new", private / "skater-parents.s3parents.new"
    run("skate3_skater_rig_export", rig, parents, before=(tpose,))
    install(rig, private / "skater-rig.s3rig", report)
    install(parents, private / "skater-parents.s3parents", report)

    clips = private / "ollie.s3clips.new"
    run("skate3_ollie_clip_export", clips, extra=CLIP_ROOTS)
    install(clips, private / "ollie.s3clips", report)

    pose = private / "ollie.s3pose.new"
    run("skate3_ollie_pose_export", pose, before=(data / "big" / "db.big", tpose), extra=POSE_CLIPS)
    install(pose, private / "ollie.s3pose", report)

    shutil.rmtree(asset_root)
    (private / "prepare-animation.json").write_text(json.dumps(report, indent=1), encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
