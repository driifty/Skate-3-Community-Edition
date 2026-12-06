"""The Christmas pack (`christmas` mods, backend/christmas.py; docs/MODDING.md "Christmas"): a package with its two glTF models (and its
placements) installs, one without a model (or with a model that is not a .glb) is refused, and a launch puts the enabled pack in the
game's christmas folder (and takes it out again), as the Weather pack is."""
from __future__ import annotations

import json
import struct
import zipfile
from pathlib import Path

import pytest

from backend.christmas import CHRISTMAS_TYPE, MODELS, check_christmas, christmas_folder, count_placements, sync_christmas
from backend.cosmetics import MANAGED_MARKER
from backend.errors import ValidationError
from backend.mod_validator import inspect_package
from backend.services import Services

from conftest import PNG


def glb(meshes: int = 1) -> bytes:
    text = json.dumps({"asset": {"version": "2.0"}, "meshes": [{"primitives": []}] * meshes}).encode()
    text += b" " * (-len(text) % 4)
    return struct.pack("<III", 0x46546C67, 2, 20 + len(text)) + struct.pack("<II", len(text), 0x4E4F534A) + text


PLACEMENTS = "format 1\nworld University\ntree 1 2 3 0 1\nlights multi\npin 0 5 0\npin 6 5 0 1.02\nworld DownTown\ntree 4 5 6\n"


def make_christmas_sce(path: Path, models: dict[str, bytes] | None = None, placements: str | None = PLACEMENTS,
                       card: bytes | None = None) -> Path:
    info = {"id": "christmas", "name": "Christmas Decorations", "version": "1.0.0", "type": CHRISTMAS_TYPE, "author": "test",
            "description": "trees and lights"}
    with zipfile.ZipFile(path, "w") as archive:
        archive.writestr("info.json", json.dumps(info))
        archive.writestr("thumb.png", PNG)
        for name, data in (models if models is not None else {m: glb() for m in MODELS}).items():
            archive.writestr(f"mod/models/{name}", data)
        if placements is not None:
            archive.writestr("mod/placements.txt", placements)
        if card is not None:
            archive.writestr("mod/textures/bulb_card.png", card)
    return path


def test_a_christmas_package_installs(services: Services, tmp_path: Path) -> None:
    package = make_christmas_sce(tmp_path / "Christmas.sce")
    inspection = inspect_package(package)
    assert inspection.metadata.type == CHRISTMAS_TYPE and inspection.warnings == []
    metadata = services.mods.install(package)
    assert metadata.id == "christmas" and metadata.type == CHRISTMAS_TYPE
    assert (services.paths.mods / "christmas" / "mod" / "placements.txt").read_text(encoding="utf-8") == PLACEMENTS


def test_a_pack_that_places_nothing_installs_with_a_warning(tmp_path: Path) -> None:
    assert any("Decoration Editor" in w for w in inspect_package(make_christmas_sce(tmp_path / "a.sce", placements=None)).warnings)
    assert any("places nothing" in w for w in inspect_package(make_christmas_sce(tmp_path / "b.sce", placements="format 1\n")).warnings)


@pytest.mark.parametrize("models, placements, message", [
    ({"bulb.glb": glb()}, PLACEMENTS, "needs mod/models/christmas_tree.glb"),
    ({"christmas_tree.glb": b"not a model at all, just some text"}, PLACEMENTS, "not a glTF 2.0 binary"),
    ({"christmas_tree.glb": glb(meshes=0)}, PLACEMENTS, "no meshes"),
    (None, "format 2\n", "format 2"),
])
def test_a_package_the_game_cannot_use_is_refused(tmp_path: Path, models, placements, message: str) -> None:
    with pytest.raises(ValidationError, match=message):
        inspect_package(make_christmas_sce(tmp_path / "bad.sce", models=models, placements=placements))


def test_the_bulb_card_is_optional_but_must_be_a_png(tmp_path: Path) -> None:
    assert inspect_package(make_christmas_sce(tmp_path / "card.sce", card=PNG)).warnings == []
    with pytest.raises(ValidationError, match="not a PNG"):
        inspect_package(make_christmas_sce(tmp_path / "bad_card.sce", card=b"GIF89a not a png"))


def test_check_christmas_counts_the_placements() -> None:
    files = {f"mod/models/{m}": glb() for m in MODELS} | {"mod/placements.txt": PLACEMENTS.encode()}
    result = check_christmas({}, list(files), files.__getitem__)
    assert result.models == tuple(f"mod/models/{m}" for m in MODELS)
    assert (result.trees, result.strings, result.worlds) == (2, 1, 2) and result.warnings == ()
    assert count_placements("# only a comment\nformat 1\n") == (0, 0, 0)


def test_a_launch_puts_the_enabled_pack_in_the_games_christmas_folder(tmp_path: Path) -> None:
    game = tmp_path / "game"
    (game / "gamedata").mkdir(parents=True)
    (game / "skate 3.exe").write_bytes(b"MZ")
    mods = tmp_path / "mods"
    (mods / "christmas" / "mod" / "models").mkdir(parents=True)
    (mods / "christmas" / "info.json").write_text(json.dumps({"id": "christmas", "type": CHRISTMAS_TYPE, "version": "1.0.0"}), encoding="utf-8")
    (mods / "christmas" / "mod" / "models" / "christmas_tree.glb").write_bytes(glb())
    folder = christmas_folder(game)
    assert folder == game / "gamedata" / "christmas"
    # the player's own pack there is never touched
    (folder / "my-own").mkdir(parents=True)
    (folder / "my-own" / "info.json").write_text("{}", encoding="utf-8")
    synced = sync_christmas(game, mods, [("christmas", "1.0.0")])
    assert list(synced.staged) == ["christmas"]
    assert (folder / "christmas" / "mod" / "models" / "christmas_tree.glb").read_bytes() == glb()
    assert (folder / "christmas" / MANAGED_MARKER).is_file()
    # disabled: the launcher's copy goes, the player's stays
    sync_christmas(game, mods, [])
    assert not (folder / "christmas").exists()
    assert (folder / "my-own" / "info.json").is_file()
