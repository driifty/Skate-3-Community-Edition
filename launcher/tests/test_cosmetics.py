"""Custom cosmetics (`cosmetics_texture` mods): package checks, the aliases equal to the game's, installs from a folder, and the
Community Edition game's cosmetics folder kept equal to the enabled mods."""
from __future__ import annotations

import json
import re
import zipfile
from pathlib import Path

import pytest

from backend.cosmetics import MANAGED_MARKER, MODEL_ALIASES, sync_cosmetics
from backend.errors import ValidationError
from backend.mod_validator import inspect_package
from backend.services import Services
from backend.verification import KIND_COMMUNITY
from conftest import PNG
from test_community_build import make_game

REPO = Path(__file__).resolve().parents[2]
JPEG = b"\xff\xd8\xff\xe0" + b"\0" * 16


def cosmetics_info(mod_id: str = "my_decks", items: list[dict] | None = None, version: str = "1.0.0") -> dict:
    return {"id": mod_id, "name": "My Decks", "version": version, "type": "cosmetics_texture",
            "cosmetic_data": items if items is not None else
            [{"image_file": "deck.png", "comsetic_category": "skateboard", "model": "skateboard", "name": "Skull Deck", "thumbnail": "thumb.png"}]}


def make_cosmetics_sce(path: Path, info: dict | None = None, files: dict[str, bytes] | None = None) -> Path:
    files = files if files is not None else {"mod/deck.png": PNG, "mod/thumb.png": PNG}
    with zipfile.ZipFile(path, "w") as archive:
        archive.writestr("info.json", json.dumps(info or cosmetics_info()))
        archive.writestr("thumb.png", PNG)
        for name, data in files.items():
            archive.writestr(name, data)
    return path


def test_a_cosmetics_package_is_valid(tmp_path: Path) -> None:
    result = inspect_package(make_cosmetics_sce(tmp_path / "decks.sce"))
    assert result.metadata.type == "cosmetics_texture" and result.warnings == []


def test_models_aliases_names_and_ids(tmp_path: Path) -> None:
    items = [{"image_file": "deck.png", "model": "longsleeve_male", "id": "a"},
             {"image_file": "deck.png", "model": "0x9CA4448C26D404CE", "id": "b"},
             {"image_file": "art.jpg", "model": "windbreaker_closed_male", "cosmetic_category": "jacket"}]
    result = inspect_package(make_cosmetics_sce(tmp_path / "m.sce", cosmetics_info(items=items), {"mod/deck.png": PNG, "art.jpg": JPEG}))
    assert len(result.warnings) == 1 and "model name" in result.warnings[0]


def test_marquee_props_and_item_codes(tmp_path: Path) -> None:
    """User, 2026-12-02: the cigarette and the backpack by name, and any Skate 1 / 2 / marquee item by the code Edit Skater copies
    (developer mode, Ctrl+C): "0x<model>:0x<variant>" (the game splits it into model and material)."""
    items = [{"image_file": "deck.png", "model": "cigarette", "id": "a"},
             {"image_file": "deck.png", "model": "backpack", "cosmetic_category": "props", "id": "b"},
             {"image_file": "deck.png", "model": "0x534D000000000001:0x0000059603E38817", "id": "c"}]
    result = inspect_package(make_cosmetics_sce(tmp_path / "p.sce", cosmetics_info(items=items), {"mod/deck.png": PNG}))
    assert result.warnings == []
    bad = [{"image_file": "deck.png", "model": "0x534d000000000001:notanid", "id": "d"}]
    with pytest.raises(ValidationError):
        inspect_package(make_cosmetics_sce(tmp_path / "q.sce", cosmetics_info(items=bad), {"mod/deck.png": PNG}))


@pytest.mark.parametrize("item, files, message", [
    ({"model": "skateboard"}, None, "image_file"),
    ({"image_file": "deck.png"}, None, "model"),
    ({"image_file": "missing.png", "model": "skateboard"}, None, "not in the package"),
    ({"image_file": "../deck.png", "model": "skateboard"}, None, "inside the package"),
    ({"image_file": "deck.bmp", "model": "skateboard"}, None, ".png or .jpg"),
    ({"image_file": "deck.png", "model": "Skate Board!"}, None, "not an alias"),
    ({"image_file": "deck.png", "model": "skateboard", "cosmetic_category": "spaceship"}, None, "cosmetic_category"),
    ({"image_file": "deck.png", "model": "skateboard"}, {"mod/deck.png": b"not an image"}, "not a PNG or JPEG"),
])
def test_bad_items_are_refused(tmp_path: Path, item: dict, files: dict | None, message: str) -> None:
    package = make_cosmetics_sce(tmp_path / "bad.sce", cosmetics_info(items=[item]), files)
    with pytest.raises(ValidationError, match=re.escape(message)):
        inspect_package(package)


def test_pbr_maps_are_found_by_name(tmp_path: Path) -> None:
    from backend.cosmetics import check_cosmetics, items_of
    files = {"mod/tee_basecolor.png": PNG, "mod/tee_normal.png": PNG, "mod/tee_roughness.png": PNG, "mod/tee_ao.jpg": JPEG,
             "mod/other_normal.png": PNG}
    info = cosmetics_info(items=[{"image_file": "tee_basecolor.png", "model": "shortsleeve_male", "name": "Tee"}])
    package = make_cosmetics_sce(tmp_path / "tee.sce", info, files)
    inspect_package(package)
    with zipfile.ZipFile(package) as archive:
        item = check_cosmetics(info, archive.namelist(), archive.read).items[0]
    assert item.maps == ("normal", "roughness", "ao") and item.pbr and "PBR" in item.shading_label
    installed = tmp_path / "installed"
    with zipfile.ZipFile(package) as archive:
        archive.extractall(installed)
    assert items_of(info, installed)[0].maps == ("normal", "roughness", "ao")


def test_named_maps_and_shading(tmp_path: Path) -> None:
    from backend.cosmetics import check_cosmetics
    files = {"mod/deck.png": PNG, "mod/maps/n.png": PNG}
    item = {"image_file": "deck.png", "model": "skateboard", "normal_file": "maps/n.png", "normal_format": "opengl", "shading": "pbr"}
    package = make_cosmetics_sce(tmp_path / "named.sce", cosmetics_info(items=[item]), files)
    with zipfile.ZipFile(package) as archive:
        checked = check_cosmetics(cosmetics_info(items=[item]), archive.namelist(), archive.read).items[0]
    assert checked.maps == ("normal",) and checked.pbr
    game = dict(item, shading="game")
    with zipfile.ZipFile(package) as archive:
        assert not check_cosmetics(cosmetics_info(items=[game]), archive.namelist(), archive.read).items[0].pbr


@pytest.mark.parametrize("extra, message", [
    ({"roughness_file": "missing.png"}, "roughness_file"),
    ({"normal_format": "vulkan"}, "normal_format"),
    ({"shading": "toon"}, "shading"),
])
def test_bad_map_fields_are_refused(tmp_path: Path, extra: dict, message: str) -> None:
    item = dict({"image_file": "deck.png", "model": "skateboard"}, **extra)
    package = make_cosmetics_sce(tmp_path / "bad_maps.sce", cosmetics_info(items=[item]))
    with pytest.raises(ValidationError, match=message):
        inspect_package(package)


GLB = b"glTF" + b"\x02\0\0\0" + b"\0" * 12  # a glTF binary's header (the launcher checks the magic only; the game reads the rest)


def test_mesh_items_and_wear_styles_are_valid(tmp_path: Path) -> None:
    """==== meshes ==== a pack of shapes (the ce_women layout): wear styles of the female tee with no image of their own (one with a
    torso skin), a skirt with its own mesh, the game's shorts under it and cloth sway."""
    from backend.cosmetics import check_cosmetics, items_of
    items = [{"id": "crop", "name": "Crop", "model": "shortsleeve_tshirt_female", "wear_style": True, "mesh_file": "crop.glb",
              "skin_mesh_file": "crop_skin.glb"},
             {"id": "off", "model": "shortsleeve_tshirt_female", "wear_style": True, "mesh_file": "off.glb", "cloth": 0.06},
             {"id": "mini", "name": "Pleated Mini", "model": "retro_shorts_female", "mesh_file": "mini.glb", "image_file": "mini.png",
              "cosmetic_category": "pants", "base_under": True, "cloth": True}]
    files = {"mod/crop.glb": GLB, "mod/crop_skin.glb": GLB, "mod/off.glb": GLB, "mod/mini.glb": GLB, "mod/mini.png": PNG}
    info = cosmetics_info("ce_women", items)
    package = make_cosmetics_sce(tmp_path / "ce_women.sce", info, files)
    assert all("model name" in w for w in inspect_package(package).warnings)
    with zipfile.ZipFile(package) as archive:
        crop, off, mini = check_cosmetics(info, archive.namelist(), archive.read).items
    assert crop.wear_style and crop.mesh == "mod/crop.glb" and not crop.image and "wear style" in crop.shading_label
    assert off.name == "off" and off.cloth == 0.06
    assert mini.mesh == "mod/mini.glb" and mini.pbr and mini.base_under and mini.cloth == 0.04
    assert "its own shape" in mini.shading_label and "under it" in mini.shading_label and "4 cm" in mini.shading_label
    shown = items_of(info)
    assert [i.name for i in shown] == ["Crop", "off", "Pleated Mini"] and shown[0].wear_style and shown[2].base_under


@pytest.mark.parametrize("item, files, message", [
    ({"model": "shortsleeve_tshirt_female", "wear_style": "yes", "mesh_file": "s.glb"}, None, "wear_style"),
    ({"model": "shortsleeve_tshirt_female", "wear_style": True}, None, "needs a \"mesh_file\""),
    ({"model": "shortsleeve_tshirt_female", "wear_style": True, "mesh_file": "gone.glb"}, None, "not in the package"),
    ({"model": "shortsleeve_tshirt_female", "wear_style": True, "mesh_file": "s.obj"}, {"mod/s.obj": GLB}, ".glb"),
    ({"model": "shortsleeve_tshirt_female", "wear_style": True, "mesh_file": "s.glb"}, {"mod/s.glb": b"not a mesh"}, "glTF"),
    ({"model": "shortsleeve_tshirt_female", "wear_style": True, "mesh_file": "s.glb", "shading": "pbr"}, None, "shading"),
    ({"model": "shortsleeve_tshirt_female", "wear_style": True, "mesh_file": "s.glb", "skin_mesh_file": "k.glb"}, None, "skin_mesh_file"),
    ({"model": "retro_shorts_female", "image_file": "deck.png", "mesh_file": "s.glb", "cloth": 0.5}, None, "cloth"),
    ({"model": "retro_shorts_female", "image_file": "deck.png", "cloth": True}, None, "needs a \"mesh_file\""),
    ({"model": "retro_shorts_female", "image_file": "deck.png", "base_under": True}, None, "needs a \"mesh_file\""),
    ({"model": "retro_shorts_female", "image_file": "deck.png", "mesh_file": "s.glb", "base_under": "yes"}, None, "base_under"),
    ({"model": "retro_shorts_female", "image_file": "deck.png", "mesh_file": "s.glb", "base_under_material": "red"}, None, "0x id"),
    ({"model": "retro_shorts_female", "image_file": "deck.png", "mesh_file": "s.glb", "shading": "game"}, None, "shading"),
])
def test_bad_mesh_items_are_refused(tmp_path: Path, item: dict, files: dict | None, message: str) -> None:
    files = files if files is not None else {"mod/s.glb": GLB, "mod/deck.png": PNG}
    package = make_cosmetics_sce(tmp_path / "bad_mesh.sce", cosmetics_info(items=[item]), files)
    with pytest.raises(ValidationError, match=re.escape(message)):
        inspect_package(package)


def test_no_items_is_refused(tmp_path: Path) -> None:
    with pytest.raises(ValidationError, match="cosmetic_data"):
        inspect_package(make_cosmetics_sce(tmp_path / "empty.sce", cosmetics_info(items=[])))


def test_a_zip_installs_like_an_sce(services: Services, tmp_path: Path) -> None:
    services.mods.install(make_cosmetics_sce(tmp_path / "decks.zip"))
    assert services.mods.get("my_decks").extra["cosmetic_data"][0]["model"] == "skateboard"


def test_a_mod_folder_installs(services: Services, tmp_path: Path) -> None:
    folder = tmp_path / "My Decks"
    (folder / "mod").mkdir(parents=True)
    (folder / "info.json").write_text(json.dumps(cosmetics_info()), encoding="utf-8")
    (folder / "thumb.png").write_bytes(PNG)
    (folder / "mod" / "deck.png").write_bytes(PNG)
    (folder / "mod" / "thumb.png").write_bytes(PNG)
    services.mods.install_path(folder)
    assert (services.paths.mods / "my_decks" / "mod" / "deck.png").read_bytes() == PNG


def test_the_launcher_example_is_valid() -> None:
    folder = REPO / "launcher" / "examples" / "example_texture_asset_mod"
    info = json.loads((folder / "info.json").read_text(encoding="utf-8"))
    names = [p.relative_to(folder).as_posix() for p in folder.rglob("*") if p.is_file()]
    from backend.cosmetics import check_cosmetics
    from backend.mod_validator import validate_metadata
    assert validate_metadata(info).type == "cosmetics_texture"
    assert [i.model for i in check_cosmetics(info, names, lambda n: (folder / n).read_bytes()).items] == ["skateboard"]


def test_the_pbr_example_is_valid() -> None:
    from backend.cosmetics import check_cosmetics
    folder = REPO / "launcher" / "examples" / "example_pbr_cosmetics"
    info = json.loads((folder / "info.json").read_text(encoding="utf-8"))
    names = [p.relative_to(folder).as_posix() for p in folder.rglob("*") if p.is_file()]
    item = check_cosmetics(info, names, lambda n: (folder / n).read_bytes()).items[0]
    assert item.pbr and item.maps == ("normal", "roughness", "metallic", "emissive")


def test_the_aliases_are_the_games() -> None:
    """backend/cosmetics.py MODEL_ALIASES and the game's kAliases (assets/src/custom_cosmetics.cpp) list the same aliases."""
    source = (REPO / "assets" / "src" / "custom_cosmetics.cpp").read_text(encoding="utf-8")
    table = source[source.index("constexpr CustomCosmeticAlias kAliases[]"):]
    table = table[:table.index("};")]
    game = dict(re.findall(r'\{"([a-z0-9_]+)", "[A-Za-z]+", "([^"]*)"', table))
    assert game == MODEL_ALIASES


def _enable(services: Services, tmp_path: Path, mod_id: str = "my_decks", version: str = "1.0.0") -> None:
    services.mods.install(make_cosmetics_sce(tmp_path / f"{mod_id}-{version}.sce", cosmetics_info(mod_id, version=version)), replace=True)
    services.mods.set_enabled(mod_id, "default", True)


def test_launching_the_community_build_copies_the_enabled_cosmetics(services: Services, tmp_path: Path) -> None:
    _enable(services, tmp_path)
    game = make_game(tmp_path / "game")
    result = services.runtime.prepare(game, "default", KIND_COMMUNITY)
    pack = game.parent / "cosmetics" / "my_decks"
    assert result.cosmetic_mods == ("my_decks",) and result.cosmetics_copied == ("my_decks",)
    assert (pack / "info.json").is_file() and (pack / "mod" / "deck.png").read_bytes() == PNG
    assert json.loads((pack / MANAGED_MARKER).read_text(encoding="utf-8"))["mod"] == "my_decks"
    again = services.runtime.prepare(game, "default", KIND_COMMUNITY)
    assert again.cosmetic_mods == ("my_decks",) and again.cosmetics_copied == ()  # unchanged: not copied again
    _enable(services, tmp_path, version="1.1.0")
    assert services.runtime.prepare(game, "default", KIND_COMMUNITY).cosmetics_copied == ("my_decks",)
    services.mods.set_enabled("my_decks", "default", False)
    assert services.runtime.prepare(game, "default", KIND_COMMUNITY).cosmetic_mods == ()
    assert not pack.exists()


def test_a_players_own_pack_is_left_alone(services: Services, tmp_path: Path) -> None:
    game = make_game(tmp_path / "game")
    own = game.parent / "cosmetics" / "my_decks"
    own.mkdir(parents=True)
    (own / "info.json").write_text("{}", encoding="utf-8")
    hand = game.parent / "cosmetics" / "by_hand"
    hand.mkdir()
    _enable(services, tmp_path)
    result = services.runtime.prepare(game, "default", KIND_COMMUNITY)
    assert result.cosmetics_blocked == ("my_decks",) and result.cosmetic_mods == ()
    assert (own / "info.json").read_text(encoding="utf-8") == "{}" and hand.is_dir()


def test_uninstalling_removes_it_from_the_game(services: Services, tmp_path: Path) -> None:
    _enable(services, tmp_path)
    game = make_game(tmp_path / "game")
    services.runtime.prepare(game, "default", KIND_COMMUNITY)
    services.mods.remove("my_decks", confirmed=True)
    services.runtime.prepare(game, "default", KIND_COMMUNITY)
    assert not (game.parent / "cosmetics" / "my_decks").exists()


def test_sync_with_nothing_enabled_makes_no_folder(tmp_path: Path) -> None:
    assert sync_cosmetics(tmp_path, tmp_path / "mods", []).staged == ()
    assert not (tmp_path / "cosmetics").exists()
