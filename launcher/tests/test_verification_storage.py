from __future__ import annotations

import hashlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from backend.paths import AppPaths
from backend.settings import SettingsService
from backend.verification import sha256_file, verify_executable


def test_hash_and_verification(tmp_path: Path) -> None:
    game = tmp_path / "game.exe"; game.write_bytes(b"native-build")
    expected = hashlib.sha256(b"native-build").hexdigest().upper()
    assert sha256_file(game) == expected
    assert verify_executable(game, expected).valid
    assert not verify_executable(game, "0" * 64).valid


def test_missing_executable(tmp_path: Path) -> None:
    result = verify_executable(tmp_path / "missing.exe")
    assert not result.valid and "does not exist" in result.error


def test_portable_paths(tmp_path: Path) -> None:
    paths = AppPaths.discover(tmp_path)
    assert paths.data.parent == tmp_path.resolve()
    assert paths.mods.is_dir() and paths.logs.is_dir()


def test_json_round_trip_and_concurrent_writes(tmp_path: Path) -> None:
    settings = SettingsService(AppPaths.discover(tmp_path))
    settings.set("game.executable", "one.exe")
    assert settings.get("game.executable") == "one.exe"
    def write(index: int) -> None: settings.set("test.value", index)
    with ThreadPoolExecutor(max_workers=4) as pool: list(pool.map(write, range(20)))
    assert isinstance(settings.get("test.value"), int)

