from __future__ import annotations

import hashlib
import json
import re
from dataclasses import dataclass
from pathlib import Path

from .game_folder import game_file, gamedata_of

# The recomp build (Skate3Recomp-Windows skate3.exe): the one exact build the launcher first supported. Its patch mods (.cea)
# are written against this exe's offsets.
RECOMP_GAME_SHA256 = "7AC30ABCFDA538112BB051BDDEC5F4E69DF3F8E1FA06E5034EB9A6D94F1BBFDB"
SUPPORTED_GAME_SHA256 = RECOMP_GAME_SHA256  # the old name

# A Community Edition build (the C++ game in this repository) changes with every build, so it cannot be pinned here: the
# build that makes the game folder (tools/make_test_folder.py) writes this stamp beside the exe with the exe's SHA-256,
# and the launcher accepts exactly that exe. A stamp that no longer matches (the exe was rebuilt or replaced) fails.
BUILD_STAMP_NAME = "sce-build.json"
BUNDLED_GAME_NAME = "skate 3.exe"  # the Community Edition game's name in its game folder

KIND_RECOMP = "recomp"
KIND_COMMUNITY = "community"
KIND_PINNED = "pinned"  # verified against a hash the caller gave


@dataclass(frozen=True)
class VerificationResult:
    path: str
    valid: bool
    actual_hash: str = ""
    error: str = ""
    kind: str = ""          # KIND_* when valid
    build_id: str = ""      # the Community Edition build id from its stamp


def sha256_file(path: Path, chunk_size: int = 1024 * 1024) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        while chunk := stream.read(chunk_size):
            digest.update(chunk)
    return digest.hexdigest().upper()


def build_stamp_path(executable: Path) -> Path:
    """The build stamp of `executable`: gamedata\\sce-build.json in a Community Edition game folder, else beside the exe."""
    return game_file(executable.parent, BUILD_STAMP_NAME)


def read_build_stamp(executable: Path) -> dict | None:
    """The Community Edition build stamp of `executable` (build_stamp_path), when there is one that names it; else None."""
    stamp = build_stamp_path(executable)
    try:
        value = json.loads(stamp.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None
    if not isinstance(value, dict) or value.get("schema_version") != 1:
        return None
    named = str(value.get("executable", ""))
    digest = str(value.get("sha256", "")).upper()
    if named.casefold() != executable.name.casefold() or not re.fullmatch(r"[0-9A-F]{64}", digest):
        return None
    return {"executable": named, "sha256": digest, "build_id": str(value.get("build_id", ""))}


def write_build_stamp(executable: Path, build_id: str = "") -> dict:
    """Stamp `executable` as a Community Edition build (used by the tools that make a game folder)."""
    value = {"schema_version": 1, "game": "Skate 3 Community Edition", "executable": executable.name,
             "sha256": sha256_file(executable), "build_id": build_id}
    data = gamedata_of(executable.parent)
    stamp = (data if data is not None else executable.parent) / BUILD_STAMP_NAME
    stamp.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")
    if data is not None:
        (executable.parent / BUILD_STAMP_NAME).unlink(missing_ok=True)  # the older copy beside the exe
    return value


def verify_executable(path: Path, expected_hash: str | None = None) -> VerificationResult:
    if not path.is_file():
        return VerificationResult(str(path), False, error="Executable does not exist or is not a file.")
    try:
        actual = sha256_file(path)
    except OSError as exc:
        return VerificationResult(str(path), False, error=f"Executable is unreadable: {exc}")
    if expected_hash is not None:
        ok = actual == expected_hash.upper()
        return VerificationResult(str(path), ok, actual, "" if ok else "Unsupported executable build.", KIND_PINNED if ok else "")
    if actual == RECOMP_GAME_SHA256:
        return VerificationResult(str(path), True, actual, kind=KIND_RECOMP)
    stamp = read_build_stamp(path)
    if stamp is not None and stamp["sha256"] == actual:
        return VerificationResult(str(path), True, actual, kind=KIND_COMMUNITY, build_id=stamp["build_id"])
    if stamp is not None:
        return VerificationResult(str(path), False, actual, "The game changed since its build stamp was written: make the game folder again.")
    return VerificationResult(str(path), False, actual, "Unsupported executable build.")
