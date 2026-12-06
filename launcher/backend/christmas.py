"""The Christmas pack: `christmas` mods (docs/MODDING.md "Christmas", research/modding/CHRISTMAS.md; user, 2026-12-05: Christmas trees and
hanging lights placed with an editor, packed into a distributable mod "with just the decorations").

A plain package (no encryption): the tree as a static glTF binary (mod/models/christmas_tree.glb), optionally the bulbs' card
(mod/textures/bulb_card.png: the bulbs are glowing cards facing the camera, since pack 1.1.0) and where everything stands,
mod/placements.txt (the game's Decoration Editor writes that file). The game reads it from `gamedata\\christmas\\<mod>`
(tools/deck_viewer/christmas_pack.hpp; the game's playtest layout passes the folder as --christmas-dir). At every launch the launcher
makes the packs it manages there equal to the active profile's enabled `christmas` mods, as it does for the Weather pack
(backend/cosmetics.py sync_pack_folder): a folder there without the launcher's marker is the player's own and is left alone. The game
uses the first pack there (by folder name).
"""
from __future__ import annotations

import json
import struct
from dataclasses import dataclass
from pathlib import Path, PurePosixPath
from typing import Any, Callable, Iterable

from .cosmetics import CosmeticsSync, sync_pack_folder
from .errors import ValidationError
from .game_folder import gamedata_of

CHRISTMAS_TYPE = "christmas"
CHRISTMAS_FOLDER = "christmas"  # in gamedata\ (christmas_folder), beside skate 3.exe in an older folder
MODELS = ("christmas_tree.glb",)
CARD = "mod/textures/bulb_card.png"  # optional: without it the game draws its own
PNG_MAGIC = b"\x89PNG\r\n\x1a\n"
MAX_CARD = 4 << 20  # the game's limit (christmas_pack.hpp build)
PLACEMENTS = "mod/placements.txt"
MAX_MODEL = 96 << 20  # the game's limit (christmas_pack.hpp read_glb)
MAX_PLACEMENTS = 16 << 20
GLB_MAGIC = 0x46546C67


@dataclass(frozen=True)
class ChristmasCheck:
    models: tuple[str, ...]  # the model files present (archive names)
    trees: int               # placements: trees, strings of lights, worlds
    strings: int
    worlds: int
    warnings: tuple[str, ...] = ()


def _inside(name: str) -> bool:
    return ".." not in PurePosixPath(name).parts


def _check_glb(name: str, data: bytes) -> None:
    if len(data) > MAX_MODEL or len(data) < 20:
        raise ValidationError(f"{name}: not a glTF binary (.glb) the game reads (empty or over {MAX_MODEL >> 20} MiB)")
    magic, version, length = struct.unpack_from("<III", data, 0)
    if magic != GLB_MAGIC or version != 2 or length != len(data):
        raise ValidationError(f"{name}: not a glTF 2.0 binary (.glb)")
    size, kind = struct.unpack_from("<II", data, 12)
    if kind != 0x4E4F534A or 20 + size > len(data):
        raise ValidationError(f"{name}: its glTF JSON chunk is missing")
    try:
        doc = json.loads(data[20:20 + size])
    except ValueError as error:
        raise ValidationError(f"{name}: its glTF JSON cannot be read ({error})") from None
    if not isinstance(doc, dict) or not doc.get("meshes"):
        raise ValidationError(f"{name}: no meshes")


def count_placements(text: str) -> tuple[int, int, int]:
    """Trees, strings of lights and worlds in a placements file (as the game reads it: skate3/modding/christmas.hpp)."""
    trees = strings = 0
    worlds = set()
    for line in text.splitlines():
        words = line.split("#", 1)[0].split()
        if not words:
            continue
        if words[0] == "format" and words[1:2] != ["1"]:
            raise ValidationError(f"{PLACEMENTS}: format {' '.join(words[1:]) or '?'} (this launcher knows format 1)")
        if words[0] == "world" and len(words) > 1:
            worlds.add(" ".join(words[1:]))
        trees += words[0] == "tree"
        strings += words[0] == "lights"
    return trees, strings, len(worlds)


def check_christmas(raw: dict[str, Any], names: Iterable[str], read: Callable[[str], bytes]) -> ChristmasCheck:
    """A `christmas` package: the tree under mod/models (a glTF binary), optionally the bulb card (a PNG) and mod/placements.txt. Without
    the tree the game draws nothing, so a pack without it is refused, as is a card that is not a PNG; a pack without placements (or
    with none in it) only draws once you place decorations in the game's Decoration Editor, a warning."""
    del raw  # (nothing in info.json is specific to the type)
    files = {n.casefold(): n for n in names if _inside(n)}
    models, warnings = [], []
    for model in MODELS:
        name = files.get(f"mod/models/{model}")
        if name is None:
            raise ValidationError(f"A Christmas pack needs mod/models/{model} (the game reads {' and '.join(MODELS)}).")
        _check_glb(name, read(name))
        models.append(name)
    if (card := files.get(CARD)) is not None:
        data = read(card)
        if len(data) > MAX_CARD or not data.startswith(PNG_MAGIC):
            raise ValidationError(f"{card}: not a PNG the game reads (a PNG of at most {MAX_CARD >> 20} MiB)")
    trees = strings = worlds = 0
    placements = files.get(PLACEMENTS)
    if placements is None:
        warnings.append(f"No {PLACEMENTS}: nothing is placed until you place decorations in the game's Decoration Editor.")
    else:
        data = read(placements)
        if len(data) > MAX_PLACEMENTS:
            raise ValidationError(f"{placements}: over {MAX_PLACEMENTS >> 20} MiB")
        trees, strings, worlds = count_placements(data.decode("utf-8", "replace"))
        if not trees and not strings:
            warnings.append(f"{placements} places nothing yet: no trees or lights in any world.")
    return ChristmasCheck(tuple(models), trees, strings, worlds, tuple(warnings))


def christmas_folder(game_dir: Path) -> Path:
    """The folder the game reads the Christmas pack from: gamedata\\christmas in a Community Edition game folder, else `christmas` beside
    skate 3.exe (the game's own default)."""
    data = gamedata_of(game_dir)
    return (data if data is not None else game_dir) / CHRISTMAS_FOLDER


def sync_christmas(game_dir: Path, mods_root: Path, enabled: Iterable[tuple[str, str]]) -> CosmeticsSync:
    """Makes the game's christmas folder hold exactly the launcher's enabled `christmas` mods (as sync_weather does)."""
    return sync_pack_folder(christmas_folder(game_dir), mods_root, enabled)
