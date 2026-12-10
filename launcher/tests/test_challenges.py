"""Challenge packs (`challenges` mods, backend/challenges.py; docs/MODDING.md "Custom Challenges"): a package with its mod/challenges.json
installs, entries the game cannot play are warnings, one without the file (or with a file that is not format-1 JSON) is refused, and a
launch puts the enabled pack in the game's challenges folder (and takes it out again), as the Christmas pack is."""
from __future__ import annotations

import json
import zipfile
from pathlib import Path

import pytest

from backend.challenges import CHALLENGES_TYPE, challenges_folder, check_challenges, count_challenges, sync_challenges
from backend.cosmetics import MANAGED_MARKER
from backend.errors import ValidationError
from backend.mod_validator import inspect_package
from backend.services import Services

from conftest import PNG

GOOD = {"format": 1, "groups": [{"title": "Street", "challenges": [
    {"id": "car_park", "title": "Car Park 1-Up", "type": "1up", "world": "DIST_University", "time_limit": 20,
     "start": {"position": [276.3, 49.8, 50.9], "heading": 90}, "wait": {"position": [267.3, 49.3, 57.4], "heading": -90}},
    {"id": "fountain", "title": "Central Fountain 1-Up", "world": "SanVanelona", "start": {"position": [1, 2, 3]}}]}]}


def make_challenges_sce(path: Path, doc: object | None = GOOD, raw: bytes | None = None) -> Path:
    info = {"id": "smokeys-challenges", "name": "Smokey's Challenges", "version": "1.0.0", "type": CHALLENGES_TYPE, "author": "test",
            "description": "sessions"}
    with zipfile.ZipFile(path, "w") as archive:
        archive.writestr("info.json", json.dumps(info))
        archive.writestr("thumb.png", PNG)
        if raw is not None:
            archive.writestr("mod/challenges.json", raw)
        elif doc is not None:
            archive.writestr("mod/challenges.json", json.dumps(doc))
        else:
            archive.writestr("mod/readme.txt", "a pack with no challenges.json")
    return path


def test_a_challenges_package_installs(services: Services, tmp_path: Path) -> None:
    package = make_challenges_sce(tmp_path / "Smokeys Challenges.sce")
    inspection = inspect_package(package)
    assert inspection.metadata.type == CHALLENGES_TYPE and inspection.warnings == []
    metadata = services.mods.install(package)
    assert metadata.id == "smokeys-challenges" and metadata.type == CHALLENGES_TYPE
    assert json.loads((services.paths.mods / "smokeys-challenges" / "mod" / "challenges.json").read_text(encoding="utf-8")) == GOOD


def test_entries_the_game_cannot_play_are_warnings() -> None:
    doc = {"format": 1, "groups": [{"challenges": GOOD["groups"][0]["challenges"] + [
        {"id": "Bad Id", "world": "w", "start": {"position": [0, 0, 0]}},
        {"id": "car_park", "world": "w", "start": {"position": [0, 0, 0]}},
        {"id": "race", "type": "race", "world": "w", "start": {"position": [0, 0, 0]}},
        {"id": "nowhere", "start": {"position": [0, 0, 0]}},
        {"id": "no_start", "world": "w"}]}]}
    result = count_challenges(doc)
    assert result.challenges == 2 and result.groups == 1 and result.worlds == ("DIST_University", "SanVanelona")
    assert len(result.warnings) == 5 and all("leaves it out" in w for w in result.warnings)
    assert any("nothing" in w or "no challenge" in w for w in count_challenges({"format": 1, "groups": []}).warnings)


@pytest.mark.parametrize("doc, raw, message", [
    (None, None, "needs mod/challenges.json"),
    (None, b"this is not json", "not JSON"),
    ({"format": 2, "groups": []}, None, "not format 1"),
    ({"format": 1}, None, "no groups"),
])
def test_a_package_the_game_cannot_read_is_refused(tmp_path: Path, doc, raw, message: str) -> None:
    with pytest.raises(ValidationError, match=message):
        inspect_package(make_challenges_sce(tmp_path / "bad.sce", doc=doc, raw=raw))


def test_check_challenges_reads_the_file() -> None:
    files = {"mod/challenges.json": json.dumps(GOOD).encode()}
    assert check_challenges({}, list(files), files.__getitem__).challenges == 2


def test_a_launch_puts_the_enabled_pack_in_the_games_challenges_folder(tmp_path: Path) -> None:
    game = tmp_path / "game"
    (game / "gamedata").mkdir(parents=True)
    (game / "skate 3.exe").write_bytes(b"MZ")
    mods = tmp_path / "mods"
    (mods / "smokeys-challenges" / "mod").mkdir(parents=True)
    (mods / "smokeys-challenges" / "info.json").write_text(json.dumps({"id": "smokeys-challenges", "type": CHALLENGES_TYPE, "version": "1.0.0"}), encoding="utf-8")
    (mods / "smokeys-challenges" / "mod" / "challenges.json").write_text(json.dumps(GOOD), encoding="utf-8")
    folder = challenges_folder(game)
    assert folder == game / "gamedata" / "challenges"
    # the player's own pack there (an in-game editor's) is never touched
    (folder / "my-challenges").mkdir(parents=True)
    (folder / "my-challenges" / "info.json").write_text("{}", encoding="utf-8")
    synced = sync_challenges(game, mods, [("smokeys-challenges", "1.0.0")])
    assert list(synced.staged) == ["smokeys-challenges"]
    assert json.loads((folder / "smokeys-challenges" / "mod" / "challenges.json").read_text(encoding="utf-8")) == GOOD
    assert (folder / "smokeys-challenges" / MANAGED_MARKER).is_file()
    sync_challenges(game, mods, [])
    assert not (folder / "smokeys-challenges").exists()
    assert (folder / "my-challenges" / "info.json").is_file()
