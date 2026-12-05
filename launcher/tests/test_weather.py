"""The Weather pack (`weather` mods, backend/weather.py; research/modding/WEATHER.md "The Weather pack"): a package with its shaders and
recordings installs, one with neither (or a shader that is not SPIR-V) is refused, and a launch puts the enabled pack in the game's
weather folder (and takes it out again), as cosmetics packs are."""
from __future__ import annotations

import json
import zipfile
from pathlib import Path

import pytest

from backend.cosmetics import MANAGED_MARKER
from backend.errors import ValidationError
from backend.mod_validator import inspect_package
from backend.services import Services
from backend.weather import SHADERS, SPLASH_SHADERS, WEATHER_TYPE, check_weather, sync_weather, weather_folder

from conftest import PNG

SPIRV = b"\x03\x02\x23\x07" + b"\x00" * 28  # the magic number and four more words


def make_weather_sce(path: Path, shaders: tuple[str, ...] = SHADERS + SPLASH_SHADERS, sounds: tuple[str, ...] = ("rain_loop.ogg", "thunder_near_1.ogg"),
                     extra: dict[str, bytes] | None = None) -> Path:
    info = {"id": "weather", "name": "Weather", "version": "1.0.0", "type": WEATHER_TYPE, "author": "test", "description": "the weather"}
    with zipfile.ZipFile(path, "w") as archive:
        archive.writestr("info.json", json.dumps(info))
        archive.writestr("thumb.png", PNG)
        for shader in shaders:
            archive.writestr(f"mod/shaders/{shader}", SPIRV)
        for sound in sounds:
            archive.writestr(f"mod/sounds/{sound}", b"OggS" + b"\x00" * 60)
        for name, data in (extra or {}).items():
            archive.writestr(name, data)
    return path


def test_a_weather_package_installs(services: Services, tmp_path: Path) -> None:
    package = make_weather_sce(tmp_path / "Weather.sce")
    inspection = inspect_package(package)
    assert inspection.metadata.type == WEATHER_TYPE and inspection.warnings == []
    metadata = services.mods.install(package)
    assert metadata.id == "weather" and metadata.type == WEATHER_TYPE
    assert (services.paths.mods / "weather" / "mod" / "shaders" / "weather_fall.vert.spv").read_bytes() == SPIRV


def test_a_pack_without_shaders_or_sounds_installs_with_a_warning(tmp_path: Path) -> None:
    no_shaders = inspect_package(make_weather_sce(tmp_path / "a.sce", shaders=()))
    assert any("no falling rain" in w for w in no_shaders.warnings)
    no_sounds = inspect_package(make_weather_sce(tmp_path / "b.sce", sounds=()))
    assert any("silent" in w for w in no_sounds.warnings)
    no_spray = inspect_package(make_weather_sce(tmp_path / "c.sce", shaders=SHADERS))  # a 1.0.0 pack: everything but the spray
    assert [w for w in no_spray.warnings if "splashes" in w] and not any("no falling rain" in w for w in no_spray.warnings)


@pytest.mark.parametrize("shaders, sounds, extra, message", [
    ((), (), {"mod/readme.txt": b"nothing"}, "needs its shaders"),
    ((), (), {"mod/shaders/weather_fall.vert.spv": b"not spir-v at all, just text"}, "not a SPIR-V shader"),
])
def test_a_package_the_game_cannot_use_is_refused(tmp_path: Path, shaders, sounds, extra, message: str) -> None:
    with pytest.raises(ValidationError, match=message):
        inspect_package(make_weather_sce(tmp_path / "bad.sce", shaders=shaders, sounds=sounds, extra=extra))


def test_check_weather_lists_shaders_and_sounds() -> None:
    files = {f"mod/shaders/{s}": SPIRV for s in SHADERS + SPLASH_SHADERS} | {"mod/sounds/b.ogg": b"x", "mod/sounds/a.ogg": b"x", "mod/sounds/LICENSE.txt": b"cc0"}
    result = check_weather({}, list(files), files.__getitem__)
    assert len(result.shaders) == 6 and result.sounds == ("mod/sounds/a.ogg", "mod/sounds/b.ogg") and result.warnings == ()


def test_a_launch_puts_the_enabled_pack_in_the_games_weather_folder(tmp_path: Path) -> None:
    game = tmp_path / "game"
    (game / "gamedata").mkdir(parents=True)
    (game / "skate 3.exe").write_bytes(b"MZ")
    mods = tmp_path / "mods"
    (mods / "weather" / "mod" / "shaders").mkdir(parents=True)
    (mods / "weather" / "info.json").write_text(json.dumps({"id": "weather", "type": WEATHER_TYPE, "version": "1.0.0"}), encoding="utf-8")
    (mods / "weather" / "mod" / "shaders" / "weather_fall.vert.spv").write_bytes(SPIRV)
    folder = weather_folder(game)
    assert folder == game / "gamedata" / "weather"
    # the player's own pack there is never touched
    (folder / "my-own").mkdir(parents=True)
    (folder / "my-own" / "info.json").write_text("{}", encoding="utf-8")
    synced = sync_weather(game, mods, [("weather", "1.0.0")])
    assert list(synced.staged) == ["weather"]
    assert (folder / "weather" / "mod" / "shaders" / "weather_fall.vert.spv").read_bytes() == SPIRV
    assert (folder / "weather" / MANAGED_MARKER).is_file()
    # disabled: the launcher's copy goes, the player's stays
    sync_weather(game, mods, [])
    assert not (folder / "weather").exists()
    assert (folder / "my-own" / "info.json").is_file()
