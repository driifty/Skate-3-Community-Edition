"""Community Edition builds: verified by their build stamp, no recomp runtime staged, the game beside the launcher adopted."""
from __future__ import annotations

import json
from pathlib import Path

from backend.services import Services
from backend.verification import (BUILD_STAMP_NAME, BUNDLED_GAME_NAME, KIND_COMMUNITY, read_build_stamp, verify_executable,
                                  write_build_stamp)
from test_patch_runtime import make_patch_sce


def make_game(folder: Path, payload: bytes = b"community-build") -> Path:
    folder.mkdir(parents=True, exist_ok=True)
    game = folder / BUNDLED_GAME_NAME
    game.write_bytes(payload)
    return game


def test_stamped_build_verifies(tmp_path: Path) -> None:
    game = make_game(tmp_path / "game")
    assert not verify_executable(game).valid  # no stamp: not a supported build
    write_build_stamp(game, "123456")
    result = verify_executable(game)
    assert result.valid and result.kind == KIND_COMMUNITY and result.build_id == "123456"


def test_stamp_must_match_the_exe(tmp_path: Path) -> None:
    game = make_game(tmp_path / "game")
    write_build_stamp(game, "1")
    game.write_bytes(b"rebuilt")  # the exe changed after the stamp was written
    result = verify_executable(game)
    assert not result.valid and "build stamp" in result.error


def test_stamp_names_its_exe(tmp_path: Path) -> None:
    game = make_game(tmp_path / "game")
    write_build_stamp(game)
    stamp = json.loads((game.parent / BUILD_STAMP_NAME).read_text(encoding="utf-8"))
    stamp["executable"] = "other.exe"
    (game.parent / BUILD_STAMP_NAME).write_text(json.dumps(stamp), encoding="utf-8")
    assert read_build_stamp(game) is None and not verify_executable(game).valid


def test_community_build_stages_nothing(services: Services, tmp_path: Path) -> None:
    services.mods.install(make_patch_sce(tmp_path / "patch.sce"))
    services.mods.set_enabled("patch_mod", "default", True)
    game = make_game(tmp_path / "game")
    result = services.runtime.prepare(game, "default", KIND_COMMUNITY)
    assert result.patch_files == 0 and not result.proxy_installed and result.not_applied == ("patch_mod",)
    assert not (game.parent / "XInput1_4.dll").exists() and not (game.parent / "Mods").exists()


def test_launcher_adopts_the_game_beside_it(tmp_path: Path) -> None:
    folder = tmp_path / "Skate 3 Community Edition"
    game = make_game(folder)
    write_build_stamp(game, "42")
    services = Services.create(folder / "launcher")
    assert services.settings.get("game.executable") == str(game)
    assert services.settings.get("setup_complete") is True
    assert services.launcher.verify().valid


def test_a_chosen_game_is_kept(tmp_path: Path) -> None:
    folder = tmp_path / "folder"
    write_build_stamp(make_game(folder), "1")
    chosen = make_game(tmp_path / "elsewhere", b"other")
    root = folder / "launcher"
    Services.create(root).settings.set("game.executable", str(chosen))
    assert Services.create(root).settings.get("game.executable") == str(chosen)
