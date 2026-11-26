"""The two-exe Community Edition game folder: launcher.exe and skate 3.exe beside gamedata\\, which holds everything else
(user, 2026-11-26: "build/playtest should have a launcher.exe and skate 3.exe all other shi is stored in the exe par gamedata")."""
from __future__ import annotations

from pathlib import Path

from backend.cosmetics import cosmetics_folder
from backend.game_settings import config_for
from backend.paths import AppPaths
from backend.services import Services
from backend.verification import BUILD_STAMP_NAME, BUNDLED_GAME_NAME, read_build_stamp, verify_executable, write_build_stamp


def make_folder(root: Path) -> Path:
    (root / "gamedata").mkdir(parents=True)
    game = root / BUNDLED_GAME_NAME
    game.write_bytes(b"community-build")
    return game


def test_launcher_state_lives_in_gamedata(tmp_path: Path) -> None:
    make_folder(tmp_path)
    paths = AppPaths.discover(tmp_path)
    home = tmp_path / "gamedata" / "launcher"
    assert paths.data == home / "data" and paths.mods == home / "mods" and paths.profiles.is_dir() and paths.logs.is_dir()
    assert sorted(p.name for p in tmp_path.iterdir()) == ["gamedata", BUNDLED_GAME_NAME]  # nothing new beside the exes


def test_without_gamedata_the_old_layout_stays(tmp_path: Path) -> None:
    paths = AppPaths.discover(tmp_path)
    assert paths.data == tmp_path / "data" and paths.mods == tmp_path / "mods"


def test_stamp_in_gamedata(tmp_path: Path) -> None:
    game = make_folder(tmp_path)
    (tmp_path / BUILD_STAMP_NAME).write_text("{}", encoding="utf-8")  # an older folder's copy beside the exe
    write_build_stamp(game, "777")
    assert (tmp_path / "gamedata" / BUILD_STAMP_NAME).is_file() and not (tmp_path / BUILD_STAMP_NAME).exists()
    assert read_build_stamp(game)["build_id"] == "777" and verify_executable(game).valid


def test_an_older_folders_stamp_still_verifies(tmp_path: Path) -> None:
    game = tmp_path / BUNDLED_GAME_NAME
    game.write_bytes(b"older")
    write_build_stamp(game, "1")  # no gamedata yet: beside the exe
    (tmp_path / "gamedata").mkdir()
    assert verify_executable(game).valid  # gamedata\ has none: the copy beside the exe is read


def test_launcher_exe_beside_the_game_adopts_it(tmp_path: Path) -> None:
    game = make_folder(tmp_path)
    write_build_stamp(game, "42")
    services = Services.create(tmp_path)  # launcher.exe's folder is the game folder itself
    assert services.settings.get("game.executable") == str(game) and services.launcher.verify().valid


def test_config_ini_in_gamedata(tmp_path: Path) -> None:
    game = make_folder(tmp_path)
    assert config_for(str(game)) == tmp_path / "gamedata" / "config.ini"
    (tmp_path / "config.ini").write_text("[mods]\n", encoding="utf-8")  # an older folder: the game moves it at its next start
    assert config_for(str(game)) == tmp_path / "config.ini"
    (tmp_path / "gamedata" / "config.ini").write_text("[mods]\n", encoding="utf-8")
    assert config_for(str(game)) == tmp_path / "gamedata" / "config.ini"


def test_cosmetics_in_gamedata(tmp_path: Path) -> None:
    make_folder(tmp_path)
    assert cosmetics_folder(tmp_path) == tmp_path / "gamedata" / "cosmetics"
    assert cosmetics_folder(tmp_path / "elsewhere") == tmp_path / "elsewhere" / "cosmetics"
