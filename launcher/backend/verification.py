from __future__ import annotations

import hashlib
from dataclasses import dataclass
from pathlib import Path

SUPPORTED_GAME_SHA256 = "7AC30ABCFDA538112BB051BDDEC5F4E69DF3F8E1FA06E5034EB9A6D94F1BBFDB"


@dataclass(frozen=True)
class VerificationResult:
    path: str
    valid: bool
    actual_hash: str = ""
    error: str = ""


def sha256_file(path: Path, chunk_size: int = 1024 * 1024) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        while chunk := stream.read(chunk_size):
            digest.update(chunk)
    return digest.hexdigest().upper()


def verify_executable(path: Path, expected_hash: str = SUPPORTED_GAME_SHA256) -> VerificationResult:
    if not path.is_file():
        return VerificationResult(str(path), False, error="Executable does not exist or is not a file.")
    try:
        actual = sha256_file(path)
    except OSError as exc:
        return VerificationResult(str(path), False, error=f"Executable is unreadable: {exc}")
    return VerificationResult(str(path), actual == expected_hash.upper(), actual, "" if actual == expected_hash.upper() else "Unsupported executable build.")

