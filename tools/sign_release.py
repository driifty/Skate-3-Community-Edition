#!/usr/bin/env python3
"""Sign a Community Edition build for the launcher's updater (launcher/backend/release_signing.py, launcher/backend/updater.py).

    python tools/sign_release.py FOLDER [--signing-key PATH] [--out PATH] [--notes]

FOLDER is a game folder (launcher.exe + skate 3.exe, e.g. build-dist\\playtest). Writes `sce-release-<build>.sig` BESIDE the
folder (its root keeps only the two exes): upload it with the two exes on the GitHub release, or put the --notes comment into
the release's notes. tools/make_test_folder.py runs this at its end when it finds the key.

The signing key (a text file, never in the repository): --signing-key, else the env SCE_RELEASE_SIGNING_KEY, else
local\\release-signing\\sce-release-signing-key.txt of this checkout (a worktree's local\\ is a junction to the main clone's).
The key is never printed or logged.
"""
from __future__ import annotations

import argparse
import json
import os
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "launcher"))
from backend.release_signing import GAME_NAME, LAUNCHER_NAME, format_signature, notes_comment, read_signing_key  # noqa: E402
from backend.verification import read_pack_build, sha256_file  # noqa: E402

KEY_ENV = "SCE_RELEASE_SIGNING_KEY"
DEFAULT_KEY = REPO / "local" / "release-signing" / "sce-release-signing-key.txt"


def find_key(given: Path | None = None) -> Path | None:
    for candidate in (given, Path(os.environ[KEY_ENV]) if os.environ.get(KEY_ENV) else None, DEFAULT_KEY):
        if candidate is not None and candidate.is_file():
            return candidate
    return None


def folder_build(folder: Path) -> str:
    """The build id of the folder's skate 3.exe: its own pack, else gamedata\\sce-build.json."""
    packed = read_pack_build(folder / GAME_NAME)
    if packed:
        return packed
    try:
        return str(json.loads((folder / "gamedata" / "sce-build.json").read_text(encoding="utf-8")).get("build_id", "")) or "unknown"
    except (OSError, ValueError):
        return "unknown"


def sign_folder(folder: Path, key: Path, out: Path | None = None) -> tuple[Path, str]:
    """Write the folder's signature file. Returns (path, signature text)."""
    folder = Path(folder)
    for name in (LAUNCHER_NAME, GAME_NAME):
        if not (folder / name).is_file():
            raise SystemExit(f"{folder} has no {name}: nothing to sign")
    build = folder_build(folder)
    hashes = {name: sha256_file(folder / name).lower() for name in (LAUNCHER_NAME, GAME_NAME)}
    text = format_signature(build, hashes, read_signing_key(key))
    target = out or folder.parent / f"sce-release-{build}.sig"
    target.write_text(text, encoding="utf-8", newline="\n")
    return target, text


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("folder", type=Path)
    ap.add_argument("--signing-key", type=Path, default=None)
    ap.add_argument("--out", type=Path, default=None)
    ap.add_argument("--notes", action="store_true", help="also print the signature as a comment for the release notes")
    a = ap.parse_args()
    key = find_key(a.signing_key)
    if key is None:
        raise SystemExit(f"no signing key: --signing-key, {KEY_ENV} or {DEFAULT_KEY}")
    path, text = sign_folder(a.folder.resolve(), key, a.out)
    print(f"signed: {path}")
    if a.notes:
        print(notes_comment(text))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
