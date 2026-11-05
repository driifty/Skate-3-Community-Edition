#!/usr/bin/env python3
"""Prepare the C++ rewrite's inputs from the user's own Skate 3 files (installer entry point).

Usage:
  python -B tools/prepare_game.py (--iso SKATE3.iso | --game default.xex|FOLDER)
                                  --title-update TU_PACKAGE [--private DIR] [--allow-unverified]
                                  [--steps tu3 code physics animation audio]

  --iso           Xbox 360 Skate 3 ISO. Extracted into <private>/game with extract-xiso
                  (downloaded once, pinned by SHA-256, into <private>/tools/extract-xiso).
  --game          default.xex or the already-extracted game folder (used as-is, never modified).
  --title-update  the TU3 Xbox LIVE package (not on the disc).
  --private       output root; must be a private/ folder (default: <repo>/private).
  --steps         which groups to run, in order (default: tu3 code physics animation audio).

Groups so far (see tools/installer_manifest.json for everything still to add):
  tu3    tools/prepare_tu3.py   - identity checks, default.xexp, staged game, tu3-mapped.bin
  code   tools/prepare_generated_code.py - TU3 listings and src/generated/*.inc transcriptions
  physics tools/prepare_physics_profiles.py - phys_tpose.txt, skater-drives.s3skel, board-v4.s3deck
  animation tools/prepare_animation_assets.py - skater rig/parents, ollie clips and poses
  audio  tools/prepare_audio.py - every decoded sample folder the runtime loads
A summary is written to <private>/prepare-game.json.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import subprocess
import sys
import urllib.request
import zipfile
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent

# Same pinned release as the sibling installer (skate 3 recomp/tools/asset_pipeline/install.py).
XISO_URL = "https://github.com/XboxDev/extract-xiso/releases/download/build-202505152050/extract-xiso-Win64_Release.zip"
XISO_SHA = "fec88d03c7efd6205ab09be4abba70c0afd0eb27a5709f0a6235b828ba5ac11e"
REQUIRED = ("default.xex", "data/big/db.big", "data/audio/audiofiles.big", "data/audio/MixMapSK8.mxb")


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def extract_xiso(tools: Path) -> Path:
    folder = tools / "extract-xiso"
    exe = next(folder.rglob("extract-xiso.exe"), None) if folder.is_dir() else None
    if exe and (folder / ".complete").read_text().strip() == XISO_SHA:
        return exe
    folder.mkdir(parents=True, exist_ok=True)
    archive = folder / "extract-xiso.zip"
    print("PREPARE_GAME downloading extract-xiso (pinned)", flush=True)
    urllib.request.urlretrieve(XISO_URL, archive)
    if sha256(archive) != XISO_SHA:
        archive.unlink()
        raise SystemExit("extract-xiso download does not match its pinned SHA-256")
    with zipfile.ZipFile(archive) as z:
        for member in z.namelist():
            target = (folder / member).resolve()
            if not target.is_relative_to(folder.resolve()):
                raise SystemExit("Unsafe path in extract-xiso archive")
        z.extractall(folder)
    (folder / ".complete").write_text(XISO_SHA)
    exe = next(folder.rglob("extract-xiso.exe"), None)
    if exe is None:
        raise SystemExit("extract-xiso.exe missing from the pinned archive")
    return exe


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    source = ap.add_mutually_exclusive_group(required=True)
    source.add_argument("--iso", type=Path)
    source.add_argument("--game", type=Path)
    ap.add_argument("--title-update", type=Path, required=True)
    ap.add_argument("--private", type=Path, default=ROOT / "private")
    ap.add_argument("--allow-unverified", action="store_true")
    ap.add_argument("--steps", nargs="+", choices=("tu3", "code", "physics", "animation", "audio"), default=["tu3", "code", "physics", "animation", "audio"])
    args = ap.parse_args()

    private = args.private.resolve()
    if "private" not in {p.lower() for p in private.parts}:
        raise SystemExit("Prepared game data must stay under a private/ folder")
    private.mkdir(parents=True, exist_ok=True)

    if args.iso:
        iso = args.iso.resolve()
        if not iso.is_file() or iso.suffix.lower() != ".iso":
            raise SystemExit("Select an Xbox 360 Skate 3 ISO")
        game = private / "game"
        if not (game / "default.xex").is_file():
            exe = extract_xiso(private / "tools")
            print("PREPARE_GAME extracting the ISO", flush=True)
            # extract-xiso expects all options before the ISO path.
            subprocess.run([str(exe), "-x", "-d", str(game), str(iso)], check=True)
    else:
        game = args.game.resolve()
        if game.is_file():
            game = game.parent
    missing = [r for r in REQUIRED if not (game / r).is_file()]
    if missing:
        raise SystemExit(f"Not a supported Skate 3 game folder ({game}); missing: {', '.join(missing)}")

    summary = {"game": str(game), "default_xex_sha256": sha256(game / "default.xex"), "steps": []}
    flags = ["--allow-unverified"] if args.allow_unverified else []
    commands = {
        "tu3": [sys.executable, "-B", str(TOOLS / "prepare_tu3.py"), str(args.title_update), str(game),
                "--private", str(private), *flags],
        "code": [sys.executable, "-B", str(TOOLS / "prepare_generated_code.py"),
                 "--image", str(private / "menu" / "tu3-mapped.bin"), "--stage", str(private / "tu3" / "game")],
        "physics": [sys.executable, "-B", str(TOOLS / "prepare_physics_profiles.py"), str(game), "--private", str(private)],
        "animation": [sys.executable, "-B", str(TOOLS / "prepare_animation_assets.py"), str(game), "--private", str(private)],
        "audio": [sys.executable, "-B", str(TOOLS / "prepare_audio.py"), str(game), "--private", str(private)],
    }
    status = 0
    for step in args.steps:
        print(f"PREPARE_GAME {step}", flush=True)
        code = subprocess.run(commands[step]).returncode
        summary["steps"].append({"step": step, "exit": code})
        if code != 0:
            status = 1
            print(f"PREPARE_GAME {step} failed (exit {code}); stopping", flush=True)
            break
    (private / "prepare-game.json").write_text(json.dumps(summary, indent=1), encoding="utf-8")
    print("PREPARE_GAME", "done" if status == 0 else "stopped", flush=True)
    return status


if __name__ == "__main__":
    raise SystemExit(main())
