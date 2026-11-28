"""A game folder with only launcher.exe and skate 3.exe (gamedata\\ deleted): the launcher's bundled stamp and default config.ini
bring it back (backend/bundled_game.py, backend/paths.py)."""
from __future__ import annotations

import json
from pathlib import Path

from backend import bundled_game
from backend.paths import AppPaths
from backend.services import Services
from backend.verification import sha256_file, verify_executable


def bare_folder(tmp_path: Path, exe_bytes: bytes = b"MZ community edition") -> tuple[Path, Path]:
    """(the folder, the launcher's resources) with skate 3.exe and a bundle that stamps it; no gamedata\\."""
    root = tmp_path / "game"
    root.mkdir()
    exe = root / "skate 3.exe"
    exe.write_bytes(exe_bytes)
    bundle = root / bundled_game.BUNDLED  # not frozen: the resources are the root itself
    bundle.mkdir()
    (bundle / "sce-build.json").write_text(json.dumps({"schema_version": 1, "game": "Skate 3 Community Edition", "executable": "skate 3.exe",
                                                        "sha256": sha256_file(exe), "build_id": "242518"}), encoding="utf-8")
    (bundle / "config.ini").write_text("online_speed = on\nonline_name =\n", encoding="utf-8")
    return root, bundle


def test_bare_folder_gets_gamedata_stamp_and_config(tmp_path: Path) -> None:
    root, _ = bare_folder(tmp_path)
    services = Services.create(root)
    data = root / "gamedata"
    assert data.is_dir() and services.paths.data == data / "launcher" / "data"  # the launcher's state is in gamedata\launcher
    assert not (root / "data").exists() and not (root / "mods").exists()  # nothing of it beside the exes
    assert (data / "sce-build.json").is_file() and (data / "config.ini").read_text(encoding="utf-8").startswith("online_speed = on")
    assert verify_executable(root / "skate 3.exe").valid
    settings = services.settings.load()
    assert settings["setup_complete"] and Path(settings["game"]["executable"]) == root / "skate 3.exe"  # no setup wizard


def test_a_different_exe_gets_no_stamp(tmp_path: Path) -> None:
    root, _ = bare_folder(tmp_path)
    (root / "skate 3.exe").write_bytes(b"MZ another build")
    paths = AppPaths.discover(root)
    assert bundled_game.restore(paths.root, paths.resources) == ["gamedata\\config.ini (the game's defaults)"]
    assert not (root / "gamedata" / "sce-build.json").exists() and not verify_executable(root / "skate 3.exe").valid


def test_existing_files_are_kept(tmp_path: Path) -> None:
    root, _ = bare_folder(tmp_path)
    data = root / "gamedata"
    data.mkdir()
    (data / "config.ini").write_text("online_speed = off\n", encoding="utf-8")
    paths = AppPaths.discover(root)
    restored = bundled_game.restore(paths.root, paths.resources)
    assert restored == ["gamedata\\sce-build.json (build 242518)"]
    assert (data / "config.ini").read_text(encoding="utf-8") == "online_speed = off\n"


def test_no_bundle_no_gamedata(tmp_path: Path) -> None:
    root = tmp_path / "old"
    root.mkdir()
    (root / "skate 3.exe").write_bytes(b"MZ")
    AppPaths.discover(root)
    assert not (root / "gamedata").exists()  # an older folder without the launcher's bundle keeps the older layout
